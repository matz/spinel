# A conditional override can still fall back to an inherited method.
class Base
  def to_ary = [2]
end
class Fallback < Base
  if ARGV.size == 1
    def to_ary = [8]
  elsif ARGV.size == 2
    def to_ary = [9]
  end
end
p [0].concat(Fallback.new, [3])
