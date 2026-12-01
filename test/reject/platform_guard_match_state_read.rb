# A frame that reads the match state runs its platform regexp guard, since
# the match sets `$~`: the guard's other branch is compiled, and its eval is
# refused.
if RUBY_PLATFORM =~ /mswin|mingw/
  eval("1")
end
p $~
