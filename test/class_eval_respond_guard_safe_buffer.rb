# A SafeBuffer-shaped class: its own aliases, a private section, an eval of a literal that only makes a proc
require "set"

module Helper
  def helper = 1
end
include Helper

class Recorder
  def method_missing(name, *args) = super
  def respond_to_missing?(name, private = false) = super
end

Pair = Struct.new(:a)
class Pair
  def q = 1
end

class SafeBuffer < String
  UNSAFE = %w[capitalize chomp upcase]

  alias_method :original_concat, :concat
  private :original_concat

  def [](*args) = super
  alias_method :slice, :[]

  def concat(value)
    super(value)
    self
  end
  alias << concat
  alias dedup -@

  UNSAFE.each do |unsafe|
    if unsafe.respond_to?(unsafe)
      class_eval <<-RUBY, __FILE__, __LINE__ + 1
        def #{unsafe}_safe = to_str.#{unsafe}
      RUBY
    end
  end

  def self.build(&block) = new.instance_eval(&block)

  private

  def set_block_back_references(block, match_data)
    block.binding.eval("proc { |m| $~ = m }").call(match_data)
  end
end

p SafeBuffer.instance_methods(false).grep(/_safe$/).sort
b = SafeBuffer.new("ab")
p b.upcase_safe, b.slice(0), (b << "c"), Pair.new(1).q, helper
