# An undef in String that an argument of a call runs comes before that
# call: String#upcase is gone there, even with an undef of the top-level
# def's name in Object behind it.
def upcase = "top"
class Object; undef upcase; end
p(("x".upcase((class String; undef upcase; end; :ascii)) rescue :gone))
