# A class-body macro writes a local with a String that an instance variable, an
# Array or the calling macro holds too: the local is that object, so what
# changes the one shows in the other. And a branch decided by a macro that
# reads a String changed since is decided where the call runs.

class Base
  def self.kept = (@kept ||= [])
  def self.tag = @tag
  def self.short? = @word.size < 4
end

module Macros
  def tagged(on)
    label = nil
    label = @tag if on
    kept << label
    attr_reader :tagged_reader
  end

  def tagged_always
    label = @tag
    kept << label
    attr_reader :always_reader
  end

  def from_array(on)
    parts = ["p#{on}", "q"]
    one = parts[0] if on
    kept << one
    parts[0] << "!"
    attr_reader :array_reader
  end

  def inner(text)
    copy = nil
    copy = text if text
    kept << copy
  end

  def outer(on)
    text = "o#{on}"
    inner(text)
    text << "?"
    attr_reader :outer_reader
  end

  def sized(n)
    word = "w#{n}"
    @word = word
    size = "long"
    word << "zz"
    size = "short" if short?
    kept << size
    attr_reader :sized_reader
  end
end

class Held < Base
  extend Macros
  @tag = "t#{1 + 1}"
  tagged true
end
Held.tag << "x"
p Held.kept, Held.kept[0].equal?(Held.tag)

class Always < Base
  extend Macros
  @tag = "t#{1 + 1}"
  tagged_always
end
Always.tag << "x"
p Always.kept, Always.kept[0].equal?(Always.tag)

class Listed < Base
  extend Macros
  from_array 1
  outer 2
end
p Listed.kept

class Sized < Base
  extend Macros
  sized 1
end
p Sized.kept
p Held.new.tagged_reader, Listed.new.array_reader, Sized.new.sized_reader
