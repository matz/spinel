class A
  NAMES = %w[a b]
  NAMES.each { |n| n }.clear
  NAMES.each { |n| class_eval "def #{n}; 1; end" }
end
p A.instance_methods(false).sort
