# A class of the native part. bin/app.rb requires this file too, so the
# program is the same with and with no native part.
class Tally
  attr_reader :name

  def initialize(name)
    @name = name
    @counts = {}
  end

  def add(word, n = 1)
    @counts[word] = (@counts[word] || 0) + n
    self
  end

  def count(word)
    @counts[word] || 0
  end

  def total
    sum = 0
    @counts.each_value { |n| sum += n }
    sum
  end

  def each_word
    @counts.keys.sort.each { |word| yield word, @counts[word] }
  end

  def self.of(name, words)
    tally = new(name)
    words.each { |word| tally.add(word) }
    tally
  end
end
