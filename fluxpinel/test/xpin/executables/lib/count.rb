# A class of the native part. main.rb requires this file too, so the
# program is the same with and with no native part.
class Count
  def initialize
    @counts = {}
  end

  def add(word)
    @counts[word] = (@counts[word] || 0) + 1
    self
  end

  def total
    sum = 0
    @counts.each_value { |n| sum += n }
    sum
  end

  # A method with a keyword parameter, and a private method. The
  # interpreter of the binary runs them from the source of this file,
  # which is in the binary.
  def top(n: 1)
    ranked.first(n)
  end

  private

  def ranked
    @counts.keys.sort_by { |word| [-@counts[word], word] }
  end
end
