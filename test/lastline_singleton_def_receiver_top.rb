# A singleton def's receiver, `def $_.m`, at the top level is the global $_
$_ = Object.new
def $_.sm = 1
p $_.sm
def reads_own = $_
p reads_own
