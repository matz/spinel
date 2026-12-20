class A
  NAMES = %w[a b]
  (if true; NAMES.each { |n| n }; end).clear
  NAMES.each { |n| class_eval "def #{n}; 1; end" }
end
p A.instance_methods(false).sort
