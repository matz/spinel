# A Hash has its own select, so the alias of Enumerable's select is another method there. (CRuby prints [[:b, 2]].)
module Enumerable
  alias sel2 select
end
p({ a: 1, b: 2 }.sel2 { |_k, v| v > 1 })
