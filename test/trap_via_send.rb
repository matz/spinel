$got = 0
Signal.send(:trap, "USR1") { $got += 1 }
Process.kill("USR1", Process.pid)
i = 0
while i < 50_000_000
  i += 1
end
p $got
j = 0
50_000_000.times { j += 1 }
p [$got, i, j]
