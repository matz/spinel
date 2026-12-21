# A `send` of a computed name in a def's receiver runs where the def does, at
# the top level, not in a method: it may activate a refinement, which is
# refused.
module M
  refine Integer do
    def foo = :refined
  end
end
def (send(("us" + "ing").to_sym, M)).bar = nil
p 1.foo
