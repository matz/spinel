# A respond_to? of an Array's element in a class body, ahead of the def of the
# name it asks: the class is none of the elements' classes, or is one of them.
class Reader
  p [1, "a", nil].map { |x| x.respond_to?(:read) }
  p [1, "a", nil][ARGV.size].respond_to?(:read)
  Info = Struct.new(:index)
  FIRST = [1][0]
  def read = 1
  def <<(row) = self
end

class Source
  def self.readable?(src) = src.respond_to?(:pull)
  p readable?([1, "a", new][ARGV.size + 2])
  p readable?([1, "a", nil][ARGV.size])
  def pull = 1
  p readable?([1, "a", new][ARGV.size + 2])
end
p Source.readable?([1, "a", Source.new][ARGV.size + 2]), Reader.new.respond_to?(:read)
