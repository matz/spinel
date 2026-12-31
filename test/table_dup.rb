# spinel: gc-stress
# The copy has its own outer Array and shares its rows with the original.
def ints
  rows = ["1:2", "3:4"].map { |l| l.split(":").map(&:to_i) }
  copy = rows.dup
  copy[0] = [9]
  copy << [7, 8]
  copy[1][0] = 30
  p rows, copy
end

def floats
  rows = [[1.5], [2.5]]
  copy = rows.dup
  copy << [3.5]
  copy[0][0] = 0.5
  p rows.length, copy.length, rows, copy
end

def cleared
  rows = [[1]]
  copy = rows.dup
  copy.clear
  p rows, copy, copy.dup
end

def mixed
  rows = [[1]]
  copy = rows.dup
  copy << ["s"]
  p rows, copy
end

def thawed
  rows = [[1, 2]].freeze
  copy = rows.dup
  copy << [3]
  p rows, copy
end
ints
floats
cleared
mixed
thawed
