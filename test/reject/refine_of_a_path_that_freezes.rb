# A refine whose target's path runs code first, here freezing the module
# (FrozenError): the refinement is refused.
module M
  refine (self.freeze && Object)::Integer do
  end
  nil
end
