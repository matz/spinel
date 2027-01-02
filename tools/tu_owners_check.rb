#!/usr/bin/env ruby
# frozen_string_literal: true

require_relative "tu_owners"

module TuInventory
  def self.compare(name, actual, expected)
    return if actual.sort == expected.sort

    missing = expected - actual
    extra = actual - expected
    duplicates = actual.tally.select { |_, n| n > 1 }.keys
    raise "#{name}: missing #{missing.inspect}, unexpected #{extra.inspect}, repeated #{duplicates.inspect}"
  end

  # Compare full paths within each configuration, never the contents of build/.
  def self.check(units, groups)
    core = TuOwners.objects(units, "core")
    parser = TuOwners.objects(units, "parser")
    rbs = groups.fetch("inline").empty? ? [] : TuOwners.objects(units, "rbs")
    compiler = core + parser + TuOwners.objects(units, "regexp") + rbs
    compare("SPINEL_OBJ", groups.fetch("core"), core)
    emit = units.filter_map { |path, unit| path.delete_prefix("src/").delete_suffix(".c") if unit.role == "emit" }
    compare("CODEGEN_MEMBERS", groups.fetch("emit"), emit)
    compare("SP_PARSE_OBJ", groups.fetch("parser"), parser)
    compare("SP_PARSE_NO_RBS_OBJ", groups.fetch("no-rbs"), parser.map do |p|
      p.sub(%r{/inline_rbs\.o\z}, "/inline_rbs_no_rbs.o")
    end)
    variants = %w[work trace san].flat_map { |v| TuOwners.objects(units, "core", "build/csrc-#{v}") }
    variants.concat(TuOwners.objects(units, "trace", "build/csrc-trace"))
    variants.concat(TuOwners.objects(units, "parser", "build/csrc-san"))
    compare("SPINEL_VARIANT_OBJS", groups.fetch("variants"), variants)
    compare("SHARE_CHECK_OBJ", groups.fetch("share"), core.map do |p|
      p.sub(%r{/(main|builtin_ops)\.o\z}, '/\1-share-check.o')
    end)

    # Libraries and shims are linked beside the compiler. They cannot hide
    # another src/ object by adding it to a support group.
    support = groups.fetch("support")
    support.each do |p|
      next if %r{\Abuild/(?:pgo-obj/)?(?:regexp|win32)/[\w-]+\.o\z}.match?(p)
      raise "unexpected support object #{p}"
    end
    libraries = ["build/libprism.a"]
    libraries << "build/librbs.a" unless rbs.empty?
    compare("SPINEL_LINK_INPUTS", groups.fetch("link"), compiler + support + libraries)
    compare("FRONTEND_LINK_OBJS", groups.fetch("audit"), compiler + support.grep(%r{/win32/}))
  end
end

if $PROGRAM_NAME == __FILE__
  begin
    units = TuOwners.read
    groups = ARGV.to_h do |arg|
      name, _, list = arg.partition("=")
      [name, list.split]
    end
    TuInventory.check(units, groups)
    puts "tu-ownership-check: pass (#{units.size} compiler sources)"
  rescue RuntimeError, KeyError, SystemCallError => e
    abort "tu-ownership-check: FAIL #{e.message}"
  end
end
