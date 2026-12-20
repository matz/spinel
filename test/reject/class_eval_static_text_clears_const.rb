class A
  NAMES = %w[a b c]
  NAMES.each { |n| class_eval "NAMES.clear if '#{n}' == 'a'; def #{n}; 1; end" }
end
p A.instance_methods(false).sort
