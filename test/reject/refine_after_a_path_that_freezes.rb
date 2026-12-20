# A statement before the refine whose constant path runs code, here freezing
# the module (FrozenError): the refinement is refused.
module M
  (self.freeze && Object)::Integer
  refine Integer do
  end
end
