# method and public_method of a name on a class value held in a box (one
# picked from an Array) raise CRuby's NameError, naming the singleton class,
# when neither the class's class methods nor the Class surface answer it:
# an instance method of the class, or a name nothing defines. Before, the
# capture made a Method that called the name on the class.
class BcvBase
  def self.cm = 1
  def inst = 2
end
class BcvKid < BcvBase
  def self.c2 = 3
end
class Object
  def bcv_omx = 4
end
[0, 1, 2].each do |i|
  k = [BcvKid, BcvBase, String][i]
  begin; m = k.method(:nope); p [k, :nope, m.name]; rescue NameError => e; p [k, :nope, e.message]; end
  begin; m = k.public_method(:nope); p [k, :nope, m.name]; rescue NameError => e; p [k, :nope, e.message]; end
  begin; m = k.method(:cm); p [k, :cm, m.name]; rescue NameError => e; p [k, :cm, e.message]; end
  begin; m = k.public_method(:cm); p [k, :cm, m.name]; rescue NameError => e; p [k, :cm, e.message]; end
  begin; m = k.method(:c2); p [k, :c2, m.name]; rescue NameError => e; p [k, :c2, e.message]; end
  begin; m = k.public_method(:c2); p [k, :c2, m.name]; rescue NameError => e; p [k, :c2, e.message]; end
  begin; m = k.method(:inst); p [k, :inst, m.name]; rescue NameError => e; p [k, :inst, e.message]; end
  begin; m = k.public_method(:inst); p [k, :inst, m.name]; rescue NameError => e; p [k, :inst, e.message]; end
  begin; m = k.method(:new); p [k, :new, m.name]; rescue NameError => e; p [k, :new, e.message]; end
  begin; m = k.public_method(:new); p [k, :new, m.name]; rescue NameError => e; p [k, :new, e.message]; end
  begin; m = k.method(:name); p [k, :name, m.name]; rescue NameError => e; p [k, :name, e.message]; end
  begin; m = k.public_method(:name); p [k, :name, m.name]; rescue NameError => e; p [k, :name, e.message]; end
  begin; m = k.method(:bcv_omx); p [k, :bcv_omx, m.name]; rescue NameError => e; p [k, :bcv_omx, e.message]; end
  begin; m = k.public_method(:bcv_omx); p [k, :bcv_omx, m.name]; rescue NameError => e; p [k, :bcv_omx, e.message]; end
  begin; m = k.method(:attr_accessor); p [k, :attr_accessor, m.name]; rescue NameError => e; p [k, :attr_accessor, e.message]; end
  begin; m = k.public_method(:attr_accessor); p [k, :attr_accessor, m.name]; rescue NameError => e; p [k, :attr_accessor, e.message]; end
  begin; m = k.method(:include); p [k, :include, m.name]; rescue NameError => e; p [k, :include, e.message]; end
  begin; m = k.public_method(:include); p [k, :include, m.name]; rescue NameError => e; p [k, :include, e.message]; end
  begin; m = k.method(:instance_method); p [k, :instance_method, m.name]; rescue NameError => e; p [k, :instance_method, e.message]; end
  begin; m = k.public_method(:instance_method); p [k, :instance_method, m.name]; rescue NameError => e; p [k, :instance_method, e.message]; end
end
p [BcvKid, BcvBase][ARGV.size].method(:cm).call
