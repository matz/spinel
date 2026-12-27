# A mixin in an iterator's block that surely runs, once or more, runs its
# hook's copy: the method the hook defines is there, as in CRuby.
module M
  def self.included(base)
    base.class_eval { def zz = 1 }
  end
end

class K
  2.times { include M }
end

class L
  [1, 2].each { [3].each { include M } }
end

p K.method_defined?(:zz), K.new.zz
p L.method_defined?(:zz), L.new.zz
