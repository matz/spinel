load "#{__dir__}/leaf.rb"
$zz_runs = ($zz_runs || 0) + 1
raise "x" if $zz_runs < 2
