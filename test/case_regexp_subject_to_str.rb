# A when or in of a Regexp converts an object subject through its to_str,
# as an explicit Regexp#=== does, where nothing else calls that to_str
class S
  def to_str = "str"
end
class N
  def to_str = "nope"
end
s = S.new
case s
when /st/ then p :when_matched
else p :when_missed
end
case N.new
when /st/ then p :n_matched
else p :n_missed
end
case s
in /st/ then p :in_matched
else p :in_missed
end
r = (s in /x/ | /tr/)
p r
case [s]
in [/st/] then p :array_matched
else p :array_missed
end
