# A list of both Symbols and Strings does not tell which `inspect` an element
# takes: the text is not compiled.
class Option
  [:boolean, "numeric"].each do |type|
    class_eval "def #{type}_name = #{type.inspect}"
  end
end

p Option.new.boolean_name
