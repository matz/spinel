# Array#find, detect and rfind count their arguments with no block too: one at most.
def refused
  p yield
rescue ArgumentError => e
  puts e.message
end
refused { [1].find(1, 2) }
refused { [1].detect(1, 2) }
refused { [1].rfind(1, 2) }
refused { ["a"].find(1, 2, 3) }
refused { [1, "a"].rfind(nil, nil) }
refused { [[1], 2][0].find(1, 2) }
refused { [1].find(1, 2) { |x| x == 2 } }
refused { [1, 2].find(nil) { |x| x == 2 } }
refused { [1].find(nil).class }
refused { [1].rfind.class }
ran = 0
refused { [1].detect((ran += 1), (ran += 1)) }
p ran
