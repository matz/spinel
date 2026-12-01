# Class comparisons beside a flat Array and no instantiated class: the
# boxed answers (sp_class_lt3 and kin) live in the class machinery, which a
# flat Array alone does not keep.
class A; end
class B < A; end
p [1]
p(B < A)
p(A <= B)
p(A <=> B)
p(B >= A)
