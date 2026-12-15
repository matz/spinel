# A reopened Symbol's alias of its own builtin method (`alias_method
# :to_s, :name`, as Active Support has it): a call of the alias on a value
# typed a Symbol at first and a Symbol or a String once the program's
# other calls widen it reaches each class's own method
class Symbol
  alias_method :to_s, :name
end

def tag_options(options)
  options.each_pair { |key, value| puts key.to_s }
end

def link(h)
  h = h.transform_keys(&:to_s)
  tag_options(h)
end

tag_options({ class: "x" })
link({ class: "y" })
p [:a, "b"].map { |k| k.to_s }
