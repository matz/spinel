# A Method bound to one of a String's in-place mutators changes the String
# itself, as in CRuby: every String slot holds the String, so the Method's
# receiver is the String it came from and another name sees the change.
s = +"abc"
t = s
s.method(:<<).call("!")
s.method(:upcase!).to_proc.call
p t
