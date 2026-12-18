# A class's own def stands in front of a module's guarded copy until the
# class removes it; a remove_method written through send, __send__, a
# splat or a block leaves the module's copy as the answer.

module Dep
  def from_dep = :dep
end
module M; end
x = 1
module M; include Dep; end

class S1; include M; def from_dep = :s1; end
class S1; send(:remove_method, :from_dep); end
class S2; include M; def from_dep = :s2; end
class S2; __send__(:remove_method, :from_dep); end
class S3; include M; def from_dep = :s3; end
class S3; remove_method(*[:from_dep]); end
class S4; include M; def from_dep = :s4; send(:remove_method, :from_dep); end
class S5; include M; def from_dep = :s5; end
class S5; class_eval { remove_method :from_dep }; end
class S6; include M; def from_dep = :s6; end
class S6; remove_method :from_dep; end

p S1.new.from_dep, S2.new.from_dep, S3.new.from_dep, S4.new.from_dep
p S5.new.from_dep, S6.new.from_dep, x

class A9; include M; def from_dep = [:a9, super]; send(:remove_method, :from_dep); end
p A9.new.from_dep
