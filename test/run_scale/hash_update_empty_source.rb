# run-scale: 1000 | 16000 | 1.5
# A boxed source can be empty, including after a prior walk.
def add(dst, src)
  dst.update(src) { |key, old, value| old + value }
end
target = {"a" => 1}
source = {"a" => 3, 1 => 4}
add(target, source)
source.clear
ARGV[0].to_i.times { add(target, source) }
p target
