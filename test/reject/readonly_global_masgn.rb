# spinel: reject-unsupported: unsupported assignment to `$$` as the variable of a for or a rescue
# A read-only global as a for's variable: CRuby raises NameError at the first assignment.
for $$ in [1, 2]
  p 1
end
