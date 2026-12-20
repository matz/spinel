# Statement and value forms share the same operation on the full slot.
alias $n $section_0123456789abcdef_section_0123456789abcdef_section_0123456789abcdef_section_0123456789abcdef_section_0123456789abcdef_section_0123456789abcdef_section_0123456789abcdef_section_0123456789abcdef_section_0123456789abcdef_section_0123456789abcdef_section_0123456789abcdef_section_0123456789abcdef_n
$n = 3
$n += 4
p ($n *= 2), $n
Csection_0123456789abcdef_section_0123456789abcdef_section_0123456789abcdef_section_0123456789abcdef_section_0123456789abcdef_section_0123456789abcdef_section_0123456789abcdef_section_0123456789abcdef_section_0123456789abcdef_section_0123456789abcdef_section_0123456789abcdef_section_0123456789abcdef_ = +"a"
Csection_0123456789abcdef_section_0123456789abcdef_section_0123456789abcdef_section_0123456789abcdef_section_0123456789abcdef_section_0123456789abcdef_section_0123456789abcdef_section_0123456789abcdef_section_0123456789abcdef_section_0123456789abcdef_section_0123456789abcdef_section_0123456789abcdef_ += "b"
Csection_0123456789abcdef_section_0123456789abcdef_section_0123456789abcdef_section_0123456789abcdef_section_0123456789abcdef_section_0123456789abcdef_section_0123456789abcdef_section_0123456789abcdef_section_0123456789abcdef_section_0123456789abcdef_section_0123456789abcdef_section_0123456789abcdef_ += "c"
p Csection_0123456789abcdef_section_0123456789abcdef_section_0123456789abcdef_section_0123456789abcdef_section_0123456789abcdef_section_0123456789abcdef_section_0123456789abcdef_section_0123456789abcdef_section_0123456789abcdef_section_0123456789abcdef_section_0123456789abcdef_section_0123456789abcdef_
class Count
  N = 5
end
Count::N += 2
p Count::N

# Hold the lhs before the RHS changes it, and read its bytes after.
def change(s)
  s << "!"
  GC.start
  "end"
end
$text = +"start"
p ($text += change($text)), $text
class Words
  @@text = +"start"
  def self.run
    p (@@text += change(@@text)), @@text
  end
end
Words.run

begin
  p ($text += 1)
rescue TypeError => e
  p e.class, $text
end
$missing_text = ["a"][2]
begin
  $missing_text += (puts "rhs"; nil)
rescue NoMethodError => e
  p e.class, $missing_text
end

class Suffix
end
def append_suffix(s)
  p ($text += s)
rescue TypeError => e
  p e.class
end
suffix = Suffix.new
append_suffix(suffix)
class Suffix
  def to_str
    GC.start
    "!"
  end
end
append_suffix(suffix)
