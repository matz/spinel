# A definition after the write cannot make the old body reachable.
class Absent
  def to_str
    proc {}.ruby2_keywords
  end
  undef_method :to_str
end
$text = "pre"
begin
  $text += Absent.new
rescue TypeError => e
  p e.class, $text
end
class Absent
  def to_str = "late"
end
