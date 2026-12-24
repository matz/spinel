class A; def self.n = "A"; end
def early = K.n
begin; p early; rescue NameError => e; puts "NE #{e.message}"; end
K = A
p K.n
p early
