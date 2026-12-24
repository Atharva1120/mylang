#pragma once
#include <cstdlib>
#include <cstdio>
#include <fstream>
#include <iostream>
#include <map>
#include <sstream>
#include <string>
#include <future>
#include <mutex>
#include <vector>


// Minimal JSON string escaper so prompts with quotes/newlines don't break the request
inline std::string jsonEscape(const std::string& s) {
    std::string out;
    for (unsigned char c : s) {
        if (c == '"') out += "\\\"";
        else if (c == '\\') out += "\\\\";
        else if (c == '\n') out += "\\n";
        else if (c == '\r') out += "\\r";
        else if (c == '\t') out += "\\t";
        else if (c >= 32 && c < 127) out += (char)c;
    }
    return out;
}


// Minimal extractor for "content":"..." from the OpenAI/NVIDIA JSON reply
inline std::string extractJsonContent(const std::string& json) {
    const std::string key = "\"content\"";
    size_t pos = json.find(key);
    if (pos == std::string::npos) return "";
    pos = json.find(':', pos + key.size());
    if (pos == std::string::npos) return "";
    pos++;
    while (pos < json.size() && (json[pos] == ' ' || json[pos] == '\t' || json[pos] == '\n' || json[pos] == '\r')) pos++;
    if (pos >= json.size() || json[pos] != '"') return ""; // value was null, not a string
    pos++; // skip opening quote

    std::string result;
    while (pos < json.size()) {
        char c = json[pos++];
        if (c == '\\' && pos < json.size()) {
            char next = json[pos++];
            if (next == 'n') result += '\n';
            else if (next == 'r') result += '\r';
            else if (next == 't') result += '\t';
            else if (next == '"') result += '"';
            else if (next == '\\') result += '\\';
            else result += next;
        } else if (c == '"') {
            break;
        } else {
            result += c;
        }
    }
    return result;
}


// Simple file-backed cache: prompt -> response
inline std::mutex g_aiMutex;
inline std::map<std::string, std::string>& aiCache() {
    static std::map<std::string, std::string> cache;
    static bool loaded = false;
    if (!loaded) {
        loaded = true;
        std::ifstream in(".ask_cache.txt");
        std::string line;
        while (std::getline(in, line)) {
            size_t tab = line.find('\t');
            if (tab != std::string::npos) {
                cache[line.substr(0, tab)] = line.substr(tab + 1);
            }
        }
    }
    return cache;
}

inline void saveCacheEntry(const std::string& prompt, const std::string& reply) {
    std::string cleanPrompt = prompt, cleanReply = reply;
    for (char& c : cleanPrompt) if (c == '\n' || c == '\t' || c == '\r') c = ' ';
    for (char& c : cleanReply) if (c == '\n' || c == '\t' || c == '\r') c = ' ';
    aiCache()[prompt] = reply;
    std::ofstream out(".ask_cache.txt", std::ios::app);
    out << cleanPrompt << '\t' << cleanReply << '\n';
}

// Fallback chain: 1. Cache -> 2. NVIDIA Nemotron API -> 3. Offline Mock
inline std::string askAI(const std::string& prompt, int callId = 0) {
    {
        std::lock_guard<std::mutex> lock(g_aiMutex);
        auto& cache = aiCache();
        auto it = cache.find(prompt);
        if (it != cache.end()) return it->second;
    }

    const char* key = std::getenv("NVIDIA_API_KEY");
    if (key && std::string(key).rfind("nvapi-", 0) == 0) {
        std::string bodyFile = ".ask_body_" + std::to_string(callId) + ".json";
        {
            std::ofstream body(bodyFile);
            body << "{\"model\":\"nvidia/nemotron-3.5-super-vl-120b-a12b\","
                 << "\"messages\":[{\"role\":\"user\",\"content\":\"" << jsonEscape(prompt) << "\"}],"
                 << "\"max_tokens\":4096}";
        }

        std::string cmd = "curl.exe -s https://integrate.api.nvidia.com/v1/chat/completions "
                          "-H \"Authorization: Bearer " + std::string(key) + "\" "
                          "-H \"Content-Type: application/json\" "
                          "-d \"@" + bodyFile + "\"";

        std::string response;
        FILE* pipe = _popen(cmd.c_str(), "r");
        if (pipe) {
            char buf[512];
            while (fgets(buf, sizeof(buf), pipe)) response += buf;
            _pclose(pipe);
        }
        std::remove(bodyFile.c_str());

        std::string content = extractJsonContent(response);
        if (!content.empty()) {
            std::lock_guard<std::mutex> lock(g_aiMutex);
            saveCacheEntry(prompt, content);
            return content;
        }
    }

    return "[mock AI] (no valid NVIDIA_API_KEY active) You asked: \"" + prompt + "\"";
}

// Run multiple prompts concurrently and return their answers in the same order
inline std::vector<std::string> askAllAI(const std::vector<std::string>& prompts) {
    std::vector<std::future<std::string>> futures;
    futures.reserve(prompts.size());
    for (size_t i = 0; i < prompts.size(); i++) {
        futures.push_back(std::async(std::launch::async, askAI, prompts[i], (int)i));
    }
    std::vector<std::string> results;
    results.reserve(prompts.size());
    for (auto& f : futures) results.push_back(f.get());
    return results;
}

