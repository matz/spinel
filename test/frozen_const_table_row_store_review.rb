TABLE = [[3.0, 2.0], [22.0, 20.0]].freeze
IT = [[1, 2], [3, 4]].freeze
def scale(t) = t.map { |r| r.map { |x| x * 2 } }
p scale(TABLE)
TABLE[0][0] = 9.5
puts "a"
IT[0][1] = 20
puts "b"
p TABLE, IT
