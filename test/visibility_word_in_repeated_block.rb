# A visibility word in a block that surely runs more than once: a call ahead of it in the block meets the method
# without the word on the first run and with it on the next
def told
  p yield
rescue NoMethodError => e
  puts e.message
end

class A; def self.f = 1; private_class_method :f; end
2.times do
  begin; p A.f; rescue NoMethodError => e; puts e.message; end
  class A; public_class_method :f; end
end

class B; def f = 1; private :f; end
[1, 2].each do
  begin; p B.new.f; rescue NoMethodError => e; puts e.message; end
  class B; public :f; end
end

class C; def f = 1; end
2.times do
  begin; p C.new.f; rescue NoMethodError => e; puts e.message; end
  class C; private :f; end
end

class D; def f = 1; end
3.times do
  told { D.new.f }
  p D.new.respond_to?(:f)
  class D; protected :f; end
end

class E; def f = 1; def g = f; private :f; end
1.times do
  told { E.new.f }
  class E; public :f; end
end
told { E.new.f }
p E.new.g

2.times do |i|
  class F; def f = 1; private :f; end
  told { F.new.f }
  class F; public :f; end
  told { F.new.f }
end
