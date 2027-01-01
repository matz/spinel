# What only Time answers (getutc, Time.utc) is a Time, whatever its receiver
# and its arguments may be: a call on it reaches no class method of the same
# name, so Page.label and the Sheet#text it calls are not compiled, though a
# value of the program may be Page.
# absent: sp_Page_s_label
# absent: sp_Sheet_text
class Sheet
  def initialize(s)
    @s = s
  end

  def text
    @s
  end
end

class Page
  def self.label
    Sheet.new("page").text
  end
end

class Time
  def label
    "time #{year}"
  end
end

def time_of(v)
  return v.getutc if v.is_a?(Time)
  Time.utc(v)
end

held = [Time.at(0), 2020, Object.const_get(ARGV[0] || "Page")]
puts time_of(held[0]).label
puts time_of(held[1]).label
puts held[2].name
