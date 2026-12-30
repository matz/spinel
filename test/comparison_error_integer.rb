# spinel: int64
# The message of a failed comparison has an Integer's value only in CRuby's Fixnum range.
def message
  yield
rescue ArgumentError, TypeError => e
  e.message
end

values = [5, -5, 4611686018427387903, -4611686018427387904, 4611686018427387904, -4611686018427387905,
          9223372036854775807, 2**70, 1.5, nil, :b]
values.each do |v|
  p message { [[], v].max }, message { ["a", v].min }, message { [[], v].sort }, message { [[], v].minmax }
end
p message { Time.at(0) < values[4] }, message { Time.at(0) < values[2] }
