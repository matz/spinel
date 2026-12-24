class Object; def everywhere = "ev"; end
class Plain; def method_missing(n, *a) = "mm:#{n}"; end
p Plain.new.everywhere
