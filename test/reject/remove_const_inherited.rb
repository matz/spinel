# The NameError through self.class::K would name the superclass.
class A; K = 1; def k = self.class::K; end
class B < A; end
A.send(:remove_const, :K)
B.new.k
