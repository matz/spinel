class A
  NAMES = %w[a b]
  NAMES.to_a.clear
  NAMES.each { |n| class_eval "def #{n}; 1; end" }
end
p A.instance_methods(false).sort
