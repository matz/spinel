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

  # The methods below have a keyword parameter. The interpreter of the
  # binary gives the keywords of its call to the native method.
  def scaled(by: 2)
    total * by
  end

  def listing(sep: ", ")
    words.map { |word| "#{word}=#{count(word)}" }.join(sep)
  end

  def self.named(name:)
    new(name)
  end

  # a native method writes an instance variable
  def rename(to:)
    @name = to
    self
  end

  # a Label, whose initialize has a keyword parameter
  def label
    Label.new(text: name).text
  end

  private

  # The private methods have no native entry that the interpreter can
  # call: the interpreter of the binary runs them from this source on the
  # native object, where it reads an instance variable, and writes one
  # with a value that fits the field.
  def words
    @counts.keys.sort
  end

  def relabel(text)
    @name = text
  end
end

# A class whose initialize has a keyword parameter.
class Label
  def initialize(text:)
    @text = text
  end

  def text
    "<#{@text}>"
  end
end

# A method of the top level of the native part. No table of the kernel
# names it: the interpreter of the binary runs it from this source.
def tally_of(words) = Tally.of("top", words)
