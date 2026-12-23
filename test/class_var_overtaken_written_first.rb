# A class that writes @@x before it includes a module that writes @@x holds
# its own @@x; once the include has run, CRuby raises RuntimeError at each
# access through both ("class variable @@x of C is overtaken by M"). An
# access before the include, or where an include under a condition did not
# run, reads the class's own.
def try
  p yield
rescue RuntimeError => e
  p [e.class, e.message]
end

class C
  @@x = 1
end
module M
  @@x = 2
end
class C
  include M
  def self.get = @@x
end
try { C.get }

class D
  @@y = 1
  def self.get = @@y
  def self.put(v) = (@@y = v)
end
module N
  @@y = 2
end
try { D.get }
D.put(5)
try { D.get }
class D
  include N if ARGV.size == 1
end
try { D.get }
class D
  include N if ARGV.size == 0
end
try { D.get }
try { D.put(7) }

class E
  @@z = 1
  def self.get = @@z
end
class F < E
  def self.get2 = @@z
end
module O
  @@z = 2
end
try { F.get2 }
class E
  include O
end
try { E.get }
try { F.get2 }
