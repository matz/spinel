# An undef in String that an argument of a call runs comes before that
# call: String#upcase is gone there, even with an undef of the top-level
# def's name in Object behind it.
def upcase = "top"
class Object; undef upcase; end
done = false
begin
  "x".upcase((class String; undef upcase; end; done = true; :ascii))
rescue NoMethodError
  p(done ? :gone : :missed_argument)
end
