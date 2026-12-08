# Conditional inclusion of a module that includes Enumerable must guard
# Enumerable#minmax at run time rather than rewriting unconditionally.
module E
  include Enumerable
end

class CNotIncluded
  include E if ARGV.length == 1
  def each
    yield 2
    yield 1
  end
end

class CIncluded
  include E if ARGV.empty?
  def each
    yield 5
    yield 3
  end
end

begin
  p CNotIncluded.new.minmax
rescue NoMethodError
  puts "NoMethodError"
end

p CIncluded.new.minmax
