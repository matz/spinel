# A search of a String with a Regexp in a variable sets the $~ of its own
# method. The $~ of the caller stays.

def at_index(s, pat) = s.index(pat, 2)
def at_index1(s, pat) = s.index(pat)
def at_rindex(s, pat) = s.rindex(pat)
def at_aref(s, pat) = s[pat]
def at_slice(s, pat) = s.slice(pat)
def at_slice_bang(s, pat) = (+s).slice!(pat)
def at_partition(s, pat) = s.partition(pat)
def at_rpartition(s, pat) = s.rpartition(pat)
def at_start(s, pat) = s.start_with?(pat)
def at_byteindex(s, pat) = s.byteindex(pat)
def at_byterindex(s, pat) = s.byterindex(pat)
%i[at_index at_index1 at_rindex at_aref at_slice at_slice_bang at_partition at_rpartition
   at_start at_byteindex at_byterindex].each do |m|
  "xx" =~ /x/
  r = send(m, "a1b2", /\d/)
  p [m, r, $~ && $~[0]]
end

# The method itself reads the match of its search.
def own_index(s, pat) = [s.index(pat), $~ && $~[0]]
def own_byterindex(s, pat) = [s.byterindex(pat), $~ && $~[0]]
def own_start(s, pat) = [s.start_with?(pat), $~ && $~[0]]
"xx" =~ /x/
p own_index("a1b2", /\d/), own_byterindex("a1b2", /\d/), own_start("a1b2", /a/), $~[0]

# byteindex and byterindex with a Regexp and a position: byte offsets.
s = "あa1b2"
p s.byteindex(/\d/), s.byteindex(/\d/, 5), s.byteindex(/\d/, 7), s.byteindex(/z/)
p s.byterindex(/\d/), s.byterindex(/\d/, 5), s.byterindex(/\d/, 3), s.byterindex(/\d/, -2)
p $~[0]
s.byteindex(/z/)
p $~

# start_with? takes a Regexp at any place.
def prefix(s, pat) = s.start_with?("z", pat)
"xx" =~ /x/
p prefix("abc", /a/), $~[0]

# A method that calls its block: the match of the block is that of the
# caller.
def through(a, i)
  yield
  a[i]
end
"x" =~ /x/
through([7], 0) { "y" =~ /y/ }
p $~[0]
def through_block(a, i, &b)
  b.call
  a[i]
end
"x" =~ /x/
through_block([7], 0) { "y" =~ /y/ }
p $~[0]
class ThroughBase
  def go(a, i) = yield
end
class ThroughSub < ThroughBase
  def go(a, i)
    super
    a[i]
  end
end
"x" =~ /x/
ThroughSub.new.go([7], 0) { "y" =~ /y/ }
p $~[0]

# A literal argument that is no Regexp: the search sets nothing.
def lit(a, h, s) = [a[0], h[:k], s.index("b"), s["1"], s.start_with?("a")]
"xx" =~ /x/
p lit([7], {k: 8}, "a1b2"), $~[0]
