# With NilClass#to_s reopened, an unmatched $~, $&, group or MatchData local
# interpolates as that method's String, as an interpolated nil does
class NilClass
  def to_s
    $calls = ($calls || 0) + 1
    "N"
  end
end
"abc" =~ /(b)(x)?/
p "#{$~}|#{$&}|#{$1}|#{$2}|#{$`}|#{$'}"
m = "abc".match(/z/)
p "<#{m}>"
def frame = "<#{$~}>"
p frame
"abc" =~ /q/
p "#{$~}#{$&}#{$1}", :"s#{$~}"
p "<#{nil}>"
p $calls
