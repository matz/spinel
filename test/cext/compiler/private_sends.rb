# frozen_string_literal: true
require_relative 'private_sends'

class Vault
  def open_one = "open"

  private

  def secret = "secret"

  protected

  def guarded(n) = n * 2
end

vault = Vault.new
p PrivateSends.open_one(vault)
p PrivateSends.secret(vault)
p PrivateSends.guarded(vault, 21)
begin
  vault.secret
rescue NoMethodError => e
  p e.message.start_with?("private method 'secret' called")
end
