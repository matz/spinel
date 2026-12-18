# spinel: reject-unsupported: super in a reopened ==, eql? or equal? of a class held by value whose method answers other than a boolean
class Symbol
  def eql?(o) = [:sym, super]
end
p :a.eql?(:a)
