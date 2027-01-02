# The interpreter runs this file; bin/nils.rb loads it. Each form stores
# nil, and a compiled call then reads the variable.
def t
  yield
rescue StandardError, NotImplementedError => e
  "#{e.class}: #{e.message}"
end

FORMS = {
  "k.x = nil" => ->(k, n) { eval("k.#{n} = nil") },
  "send" => ->(k, n) { k.send(:"#{n}=", nil) },
  "k&.x = nil" => ->(k, n) { eval("k&.#{n} = nil") },
  "k.x, y = nil, 1" => ->(k, n) { eval("k.#{n}, y = nil, 1") },
  "instance_variable_set" => ->(k, n) { k.instance_variable_set(:"@#{n}", nil) }
}.freeze

%i[list text table time regexp other job].each do |n|
  FORMS.each do |form, set|
    k = Plain.new
    puts "Plain #{n} #{form}: #{t { set.call(k, n); "stored" }}; #{t { k.call(n) }}"
  end
end
{ list: :list_sum, text: :text_size, table: :table_a, other: :other_val }.each do |n, call|
  FORMS.each do |form, set|
    [Cleared.new, Started.new.start].each do |k|
      # @other of Started is nil in the program only until `start`
      late = n == :other && k.is_a?(Started)
      puts "#{k.class} #{n} #{form}: #{t { set.call(k, n); "stored" }}; #{late && form != "instance_variable_set" ? k.other.inspect : t { k.public_send(call) }}"
    end
  end
end
m = Members.one
puts "Member: #{t { m.list = nil; "stored" }}; #{t { Members.sum(m) }}"
