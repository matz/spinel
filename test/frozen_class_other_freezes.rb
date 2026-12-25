# a freeze of an instance is not one of its class; each of the others below freezes a class
def try = (yield; puts "ok") rescue puts("#{$!.class}: #{$!.message}")

class A
  def lock = freeze
  def lock_other(k) = k.class_eval { freeze }
  def self.seal = freeze
end
BLANK = Object.new.freeze
p A.new.lock.frozen?, BLANK.frozen?
try { class A; X = 1; end }

class B; end
A.new.lock_other(B)
try { class B; Y = 1; end }

module Sealer
  def seal = freeze
end
class C; extend Sealer; end
C.seal
try { class C; Y = 1; end }

def top_seal = freeze
class D; top_seal; end
try { class D; Y = 1; end }

class Object
  def object_seal = self.freeze
end
class E; end
E.object_seal
try { class E; Y = 1; end }

A.seal
try { class A; Z = 1; end }

# an Object.new of the program's own answers a class here
class F; end
class Object
  def self.new = F
end
Object.new.freeze
try { class F; Y = 1; end }
