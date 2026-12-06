class A; def tag = :a; end
class B; def tag = :b; end
if [1, 2].size > 1
  Pick = A
else
  Pick = B
end
