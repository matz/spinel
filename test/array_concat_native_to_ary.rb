require 'stringio'
class StringIO
  def to_ary = [[1], 7][ARGV.size]
end
p [0].concat(StringIO.new)
begin
  [0].freeze.concat(StringIO.new)
rescue FrozenError
  p :frozen
end
