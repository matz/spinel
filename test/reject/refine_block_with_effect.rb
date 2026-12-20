# A refine block runs when `refine` does, `using` or not: one that does more
# than define methods (here it prints) stays, and the refinement is refused.
module M
  refine Integer do
    puts "block ran"
  end
end
