# Names given as values: is_a? stays Object's, and keywords reach an each that takes them
class K
  extend Enumerable
  def self.each
    yield 3
    yield 1
    self
  end
end
p K.respond_to?(:is_a?), K.is_a?(Class), K.is_a?(Enumerable), K.kind_of?(Module)
n = ARGV.empty? ? :is_a? : :map
p K.send(n, Class), K.send(:kind_of?, Class), K.method(:is_a?).call(Class)

class Keyed
  extend Enumerable
  def self.each(by: 1)
    yield 3 * by
    yield 1 * by
    self
  end
end
p Keyed.to_a(by: 2)
p Keyed.method(:to_a).call(by: 2), Keyed.send(:to_a, by: 3), Keyed.send(:to_a)
p Keyed.send(:find, by: 2) { |x| x < 5 }, Keyed.send(:detect) { |x| x < 2 }, Keyed.send(:find, nil) { |x| x > 9 }
p Keyed.send(:reverse_each, by: 2) { |x| p x }
begin
  Keyed.send(:each_entry, by: 2) { |x| p x }
rescue ArgumentError => e
  puts e.message
end
begin
  p Keyed.send(:each_with_index, by: 2) { |x, i| p [x, i] }
rescue ArgumentError => e
  puts e.message
end
