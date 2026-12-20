# A method_added hook defined by define_method with a literal name would see
# the refine block's def (here it prints): the refinement is refused.
class Module
  define_method(:method_added) { |n| puts "hook #{n}" if n == :sample }
end
module M
  refine Integer do
    def sample = 1
  end
end
