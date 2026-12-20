# A refine block's def on a receiver runs the receiver when the block does
# (here it prints): the refinement is refused.
module M
  refine Integer do
    def (Object.tap { puts "receiver ran" }).foo; end
  end
end
