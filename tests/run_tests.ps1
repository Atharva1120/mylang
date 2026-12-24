$expected = @(
    "99", "10", "14",
    "0", "1", "3", "4",
    "4", "2", "4", "array",
    "120"
)

$actual = .\mylang.exe tests\core_test.my
$passed =$true

for ($i = 0; $i -lt $expected.Count; $i++) {
    if ($actual[$i] -ne $expected[$i]) {
        Write-Host "FAIL line $($i+1): expected '$($expected[$i])', got '$($actual[$i])'" -ForegroundColor Red
        $passed =$false
    }
}

if ($passed -and $actual.Count -eq$expected.Count) {
    Write-Host "ALL $($expected.Count) TESTS PASSED!" -ForegroundColor Green
} else {
    Write-Host "Line count: expected $($expected.Count), got $($actual.Count)" -ForegroundColor Yellow
}
