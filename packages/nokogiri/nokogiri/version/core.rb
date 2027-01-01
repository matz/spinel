# frozen_string_literal: true

# spinel: what the gem's other files ask of the platform, without
# VersionInfo (which require "nokogiri/version" still loads, with
# VERSION_INFO): the C extension over libxml2, never JRuby.
module Nokogiri
  # :nodoc:
  def self.uses_libxml?(requirement = nil)
    return true unless requirement

    # (the gem compares the loaded libxml2 with a Gem::Requirement; that
    # needs VersionInfo, which require "nokogiri/version" loads)
    VersionInfo.uses_libxml?(requirement)
  end

  # :nodoc:
  def self.uses_gumbo?
    uses_libxml? # TODO: replace with Gumbo functionality
  end

  # :nodoc:
  def self.jruby?
    false
  end

  # :nodoc: (none: the extension is linked against the system libxml2)
  def self.libxml2_patches
    []
  end
end
