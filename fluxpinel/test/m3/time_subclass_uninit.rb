# an uninitialized instance of a subclass of Time raises wherever its instant is read
def t(n); r = yield; puts "#{n}: #{r.inspect}"; rescue StandardError => e; puts "#{n}: #{e.class}: #{e.message.sub(/0x\h+/, '')}"; end
class Z < Time; end
S = Struct.new(:a); class O; def initialize(a) = @a = a; end
def z = Z.allocate
t("interp") { "#{z}" }
t("puts") { puts [z]; 1 }
t("puts1") { puts z; 1 }
t("p") { p z; 1 }
t("inspect") { [z].inspect }
t("join") { [z].join }
t("fmt s") { "%s" % z }
t("fmt p") { "%p" % z }
t("format") { format("%s", z) }
t("hash inspect") { {a: z}.inspect }
t("struct") { S.new(z).inspect }
t("struct to_s") { S.new(z).to_s }
t("obj") { O.new(z).inspect.sub(/0x\h+/, '') }
t("cat") { "a" + z.to_s }
t("strftime") { z.strftime("%Y") }
t("spaceship") { Time.at(1) <=> z }
t("spaceship2") { z <=> Time.at(1) }
t("plain ==") { Time.at(0) == z }
t("plain !=") { Time.at(0) != z }
t("plain <") { Time.at(1) < z }
t("plain >") { Time.at(1) > z }
t("plain -") { Time.at(1) - z }
t("plain between") { Time.at(1).between?(z, z) }
t("plain clamp") { Time.at(1).clamp(z, z) }
t("sort") { [Time.at(1), z].sort.size }
t("sort2") { [z, z].sort.size }
t("max") { [Time.at(1), z].max.class }
t("min") { [z, Time.at(1)].min.class }
t("sort_by") { [Time.at(1), Time.at(2)].sort_by { z }.size }
t("range") { (Time.at(0)..z).class }
t("range cover") { (Time.at(0)..Time.at(9)).cover?(z) }
t("range ===") { (Time.at(0)..Time.at(9)) === z }
t("range inspect") { (z..z).inspect }
t("range to_s") { (z..z).to_s }
t("struct hash") { S.new(z).hash.class }
t("struct ==") { [S.new(z) == S.new(z), S.new(z).eql?(S.new(z))] }
t("arr hash") { [z].hash.class }
t("arr ==") { [Time.at(0)] == [z] }
t("include") { [Time.at(0)].include?(z) }
t("index") { [z].index(Time.at(0)) }
t("eql plain") { Time.at(0).eql?(z) }
t("case") { case z when Time.at(0) then 1 else 2 end }
t("key") { {Time.at(0) => 1}[z] }
t("uniq") { [Time.at(0), z].uniq.size }
t("marshal") { Marshal.dump(z).bytesize }
t("marshal arr") { Marshal.dump([z]).bytesize }
t("at") { Time.at(z).to_i }
t("at2") { Time.at(z, 1).to_i }
t("sleep") { sleep(z) }
t("utime") { File.utime(z, z, "/nonexistent") }
t("new from") { Time.new(z) }
t("plain +") { Time.at(1) + z }
t("to_i") { z.to_i }
t("to_f") { z.to_f }
t("to_r") { z.to_r }
t("year") { z.year }
t("zone") { z.zone }
t("utc_offset") { z.utc_offset }
t("monday?") { z.monday? }
t("round") { z.round }
t("succ") { z.succ.class }
t("floor") { z.floor }
t("zone obj") { z.to_date }
t("coerce float") { Float(z) }
t("dup") { z.dup.class }
t("clone") { z.clone.class }
t("freeze inspect") { z.freeze.inspect }
t("instance_variables") { z.instance_variables }
t("respond") { z.respond_to?(:year) }
t("send") { z.send(:year) }
t("public_send") { z.public_send(:to_s) }
t("method") { z.method(:year).call }
t("symproc") { [z].map(&:year) }
t("symproc to_s") { [z].map(&:to_s) }
t("then") { z.then { _1.to_i } }
t("array -") { [z] - [Time.at(0)] }
t("array - plain first") { [Time.at(0)] - [z] }
t("array eql?") { [z].eql?([Time.at(0)]) }
t("array eql? itself") { [z].eql?([z]) }
t("Rational") { Rational(z) }
t("plain -") { [Time.at(0)] - [Time.at(0)] }
class M < Time; def marshal_dump = [to_i]; def marshal_load(a) = (@v = a); end
def z = Marshal.load(Marshal.dump(M.at(5)))
t("loaded interp") { "#{z}" }
t("loaded puts") { puts [z]; 1 }
t("loaded to_s") { z.to_s }
