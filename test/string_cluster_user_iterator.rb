class Other
  def each_grapheme_cluster
    yield "other"
  end
end

["a\u0301b", Other.new].each do |value|
  value.each_grapheme_cluster { |cluster| p cluster }
end
