d = Array.new(2) { mk { |q| q } if ARGV.size > 99; [0, 0] }
def mk = [3, 4]
h = [mk, [1, 2]]
h[0][1] += 1.5
p h
