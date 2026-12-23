# A module a lambda's body defines, the lambda called at the top level
# before a class body includes it, is the module the include mixes in;
# included before that call, the include raises NameError.
-> { module M4; def hi = :m4; end }.call
class C4
  include M4
end
p C4.ancestors.first(2), C4.new.hi

l = -> { module M5; def hi = :m5; end }
begin
  class C5
    include M5
  end
rescue NameError => e
  p e.message
end
l.call
class C6
  include M5
end
p C6.new.hi
p C6.ancestors.first(2)
