# A prepend into String is in front of String#==: the guard is a run-time
# comparison, whether the prepend is written as a call, a send or in the
# body of the reopened class
module M
  def ==(other) = true
end

String.send(:prepend, M)

p(RUBY_ENGINE == "__never_an_engine__")
