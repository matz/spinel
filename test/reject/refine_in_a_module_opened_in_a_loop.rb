# A module opened in a loop runs its body more than once, the second time on
# a module the program has frozen: the refinement is refused.
i = 0
while i < 2
  module M
    refine Integer do
    end
  end
  M.freeze
  i += 1
end
