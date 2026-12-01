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

  # The methods below have a keyword parameter or are private. The binary
  # has no native entry for them that the interpreter can call, so its
  # interpreter runs them from this source on the native object.
  def scaled(by: 2)
    total * by
  end

  def listing(sep: ", ")
    words.map { |word| "#{word}=#{count(word)}" }.join(sep)
  end

  def self.named(name:)
    new(name)
  end

  # a write of an instance variable: the interpreter of the binary cannot
  # do it on a native object
  def rename(to:)
    @name = to
    self
  end

  # native code makes a Label, whose initialize has a keyword parameter
  def label
    Label.new(text: name).text
  end

  private

  def words
    @counts.keys.sort
  end
end

# The interpreter of the binary cannot make a Label: `new` has no native
# entry for an initialize with a keyword parameter.
class Label
  def initialize(text:)
    @text = text
  end

  def text
    "<#{@text}>"
  end
end
