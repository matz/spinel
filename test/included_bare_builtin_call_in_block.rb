# Bare builtin calls inside iterator blocks in a module included into both a
# builtin class (String) and a user class (Note), with block-param shadowing.

module TagFmt
  def tagged
    [1, 2].map { |n| "#{strip.upcase}-#{n}" }
  end

  def shadowed
    ["x", "y"].map { |upcase| "#{upcase}:#{length}" }
  end
end

class String
  include TagFmt
end

class Note
  include TagFmt
  def strip = "note"
  def length = 99
end

p "  hi  ".tagged
p Note.new.tagged
p "abc".shadowed
p Note.new.shadowed
