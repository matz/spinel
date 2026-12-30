# A leading empty BINARY String sets Array#join's initial encoding, even when
# the result is empty or followed by ASCII text, while a non-ASCII UTF-8
# separator or element upgrades it to UTF-8.
p ["".b].join.encoding
p ["".b].join("é").encoding
p ["".b, "".b].join.encoding
p ["".b, "".b].join("é").encoding
p ["".b, "a"].join.encoding
p ["a", "".b].join.encoding
p ["".b, "é"].join.encoding
p ["", ""].join("a".b).encoding
p ["", ""].join("\xff".b).encoding

# Mixed PolyArray paths (nil, Integer, nested Array).
p ["".b, nil].join.encoding
p ["".b, 1].join.encoding
p ["".b, []].join.encoding
p [nil, "\xff".b].join.encoding
p [nil, "".b].join.encoding == Encoding::BINARY
p [1, "".b].join.encoding == Encoding::BINARY
p [["".b]].join("é").encoding == Encoding::BINARY
