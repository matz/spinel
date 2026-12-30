ascii = (+"abc").force_encoding("US-ASCII")
high = (+"\xff").force_encoding("US-ASCII")
p [].join.encoding.name
p [nil].join.encoding.name
p [1, 2].join.encoding.name
p [1, 2].join("\xff".b).encoding.name
p [1.0, 2.0].join.encoding.name
p [1.0].join.encoding.name
p [nil, "".b].join.encoding.name
p [1, "a"].join.encoding.name
p [["".b]].join.encoding.name
p [["a".b]].join.encoding.name
p [[["".b, "a"]], "b"].join.encoding.name
p [[], "abc"].join.encoding.name
p ["", ["a".b]].join.encoding.name
p ["".b, ["a"]].join.encoding.name
p [ascii, "b"].join.encoding.name
p [ascii, 1].join.encoding.name
p [high, "x"].join.encoding.name
p [high, "x"].join.valid_encoding?
p ["a", "b"].join(high).encoding.name
p ["a", "b"].join(high).valid_encoding?
p [nil, "x"].join("é").encoding.name
p [true, "a"].join.encoding.name
p [:abc, "x"].join.encoding.name
p [1.0, "a"].join.encoding.name
begin
  p [high, "é"].join
rescue Encoding::CompatibilityError => error
  p error.message
end

class Text
  def to_s = "a"
end
class Binary
  def to_str = "a".b
end
class Rows
  def to_ary = ["a".b]
end
p [Text.new].join.encoding.name
p [Binary.new].join.encoding.name
p [Rows.new].join.encoding.name
p [Object.new].join.encoding.name
p [{}].join.encoding.name
p [{a: 1}].join.encoding.name
p [/x/].join.encoding.name
p [(1..2)].join.encoding.name
p [nil].join.encoding.name
p [1.0].join.encoding.name
p ["a"].join.encoding.name
p [[], "".b].join.encoding.name
p ["".b, []].join.encoding.name
p [[]].join.encoding.name
p [1,2].join.encoding.name
p [{ "a" => 1 }].join.encoding.name
p [{1 => "a"}].join.encoding.name
p [{x: "é"}].join.encoding.name
p [("a".."b")].join.encoding.name
p [/é/].join.encoding.name
p ["A".b, [1, "b"]].join.encoding.name
p ["",nil,"".b].join.encoding.name

class Café
end
p [Café.new].join.encoding.name
p [Café.new, "é"].join.encoding.name
p [/x/u].join.encoding.name
p [/x/n].join.encoding.name
