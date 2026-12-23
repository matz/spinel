# A refine in a core module's body reopens it, and it may be frozen before
# (FrozenError): the refinement is refused.
Kernel.freeze
module Kernel
  refine Integer do
  end
  nil
end
