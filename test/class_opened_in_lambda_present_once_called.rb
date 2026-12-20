# A class or module opened in a lambda or proc body is there once the body
# has run: a read ahead of the call raises NameError and defined? answers
# nil, as for a header under a branch.

p defined?(K)
begin
  p M
rescue NameError => e
  puts e.message
end
-> { class K; def hi = :hi; end; module M; def self.m = :m; end }.call
p defined?(K)
p M, K.new.hi, M.m

def peek = defined?(Later) ? Later.new.v : :none
p peek
make = proc do
  class Later
    def v = 42
  end
end
p peek
make.call
p peek

never = lambda { class Never; end }
p defined?(Never)
begin
  Never
rescue NameError => e
  puts e.message
end

class K
  def bye = :bye
end
p K.new.bye
