# A refine whose target is no Class or Module raises TypeError when it runs:
# the call stays, and the refinement is refused.
X = 1
module M
  refine X do
  end
end
