# frozen_string_literal: true
require "tmpdir"

Dir.mktmpdir do |d|
  Dir.chdir(d) do
    Dir.mkdir("sub")
    File.write("sub/f", "hello\nworld\n")

    # 1. Blockless Dir.foreach / Dir.each_child / File.foreach / IO.foreach with
    #    keyword or extra arguments do not call inspect at Enumerator creation
    bad_dir = Object.new
    bad_dir.define_singleton_method(:to_path) { "sub" }
    bad_dir.define_singleton_method(:inspect) { raise "dir_inspect_boom" }

    ed1 = Dir.foreach(bad_dir, encoding: "UTF-8")
    ed2 = Dir.each_child(bad_dir, encoding: "UTF-8")
    p dir_kw_enum: [ed1.class, ed1.to_a.sort, ed2.class, ed2.to_a.sort]
    p dir_kw_insp: [(ed1.inspect rescue $!.message), (ed2.inspect rescue $!.message)]

    bad_file = Object.new
    bad_file.define_singleton_method(:to_path) { "sub/f" }
    bad_file.define_singleton_method(:inspect) { raise "file_inspect_boom" }

    ef1 = File.foreach(bad_file, "\n", encoding: "UTF-8")
    ef2 = IO.foreach(bad_file, "\n", encoding: "UTF-8")
    p file_kw_enum: [ef1.class, ef1.to_a, ef2.class, ef2.to_a]
    p file_kw_insp: [(ef1.inspect rescue $!.message), (ef2.inspect rescue $!.message)]

    e_to = bad_file.to_enum(:foo, bad_dir, encoding: "UTF-8")
    p to_enum_lazy: [e_to.class, (e_to.inspect rescue $!.message)]

    # 2. Singleton to_io on builtin String and Array receivers
    f = File.open("sub/f")
    s = +"/no/such/path/at/all"
    s.define_singleton_method(:to_io) { f }
    a = []
    a.define_singleton_method(:to_io) { f }
    p str_to_io: [File.exist?(s), File.size(s), File.file?(s), File.directory?(s), FileTest.exist?(s), FileTest.size(s)]
    p ary_to_io: [File.exist?(a), File.size(a), File.file?(a), File.directory?(a), FileTest.exist?(a), FileTest.size(a)]
    p dir_exist_to_io: [Dir.exist?(s), Dir.exist?(a)]
    f.close

    # 3. Non-nil non-IO to_io raises TypeError; nil to_io falls back to to_path / String
    class BadToIO
      def to_io = "not_an_io"
      def to_path = "sub/f"
    end
    class IntToIO
      def to_io = 123
      def to_path = "sub/f"
    end
    class NilToIO
      def to_io = nil
      def to_path = "sub/f"
    end
    class PrivToIO
      private def to_io = 123
      def to_path = "sub/f"
    end
    class StatToIO
      def to_io = File.stat("sub/f")
      def to_path = "sub/f"
    end
    class NilToIOOnly
      def to_io = nil
    end
    s_bad = +"sub/f"
    s_bad.define_singleton_method(:to_io) { 123 }
    s_nil = +"sub/f"
    s_nil.define_singleton_method(:to_io) { nil }

    [
      [:bad_path, BadToIO.new],
      [:int_path, IntToIO.new],
      [:nil_path, NilToIO.new],
      [:priv_path, PrivToIO.new],
      [:stat_path, StatToIO.new],
      [:nil_only, NilToIOOnly.new],
      [:str_bad, s_bad],
      [:str_nil, s_nil],
    ].each do |lbl, obj|
      r_ex = begin; [:ok, File.exist?(obj)]; rescue => e; [:err, e.class, e.message]; end
      r_sz = begin; [:ok, File.size(obj)]; rescue => e; [:err, e.class, e.message]; end
      r_fl = begin; [:ok, File.file?(obj)]; rescue => e; [:err, e.class, e.message]; end
      r_de = begin; [:ok, Dir.exist?(obj)]; rescue => e; [:err, e.class, e.message]; end
      p [lbl, exist: r_ex, size: r_sz, file: r_fl, dir_exist: r_de]
    end
  end
end
