# A refine of `Other::Integer`, which the scope's const_missing answers with
# a value no Class or Module (TypeError): the refinement is refused.
class Other
  def self.const_missing(n) = 1
end
module M
  refine Other::Integer do
  end
end
