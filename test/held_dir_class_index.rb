# `held[pattern]` on a value that is the class Dir globs, as it does on the
# constant, whether the call gives a block or a splat.
class Holder
  attr_accessor :held

  def initialize(held) = @held = held
  def index(x) = held[x]
  def dotted(x) = held.[](x)
  def splat(*args) = held[*args]
  def splat_block(*args, &block) = held.[](*args, &block)
  def block(x, &block) = held.[](x, &block)
end

def tell(tag)
  r = begin
    yield
  rescue NoMethodError, ArgumentError, TypeError => e
    "#{e.class}: #{e.message}"
  end
  puts "#{tag}: #{r.inspect}"
end

here = File.dirname(__FILE__)
names = [File.join(here, "held_dir_class_inde[x].rb"), File.join(here, "held_dir_class_index.r[b]")]
list = [[Dir, names[0], names[1]], [Array, 3, 4], [Hash, [[1, 2]], 5], [[10, 20, 30], 1, 2], [{ 1 => 5 }, 1, 2],
        ["abcd", 1, 2], [String, 1, 2], [nil, 1, 2]]
list.each do |held, x, y|
  h = Holder.new(held)
  puts "-- #{held.inspect}"
  short = ->(v) { v.is_a?(Array) ? v.map { |e| e.is_a?(String) ? File.basename(e) : e } : v }
  tell("index") { short.(h.index(x)) }
  tell("dotted") { short.(h.dotted(x)) }
  tell("splat") { short.(h.splat(x)) }
  tell("splat block") { short.(h.splat_block(x)) }
  tell("block") { short.(h.block(x) { |e| raise e }) }
  tell("two") { short.(h.splat(x, y)) }
  tell("two block") { short.(h.splat_block(x, y) { |e| raise e }) }
end
tell("not a path") { Holder.new(Dir).index(3) }
