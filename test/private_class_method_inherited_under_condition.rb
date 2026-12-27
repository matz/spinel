# A private_class_method under a run-time condition on a class method a
# superclass defines: the subclass's call raises once the word has run,
# and runs the method where it did not
class P
  def self.mk = :mk
end
class C < P; end
class E < P; end
if ENV["SPINEL_TEST_UNSET_VARIABLE"]
  class C
    private_class_method :mk
  end
end
unless ENV["SPINEL_TEST_UNSET_VARIABLE"]
  class E
    private_class_method :mk
  end
end
p((C.mk rescue $!.class), (E.mk rescue $!.class), P.mk)
