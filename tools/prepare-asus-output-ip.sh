#!/bin/sh
set -eu
umask 077

plan=$(mktemp -d /tmp/ss-tunnel-output-ip.XXXXXXXX)
set_name="ss_tunnel_dst_$$"
created=0
ready=0
cleanup() {
    if [ "$created" -eq 1 ]; then
        ipset destroy "$set_name"
    fi
    if [ "$ready" -eq 0 ]; then
        rm -f "$plan/filter" "$plan/original.rules" "$plan/destinations" \
            "$plan/ipset.restore" "$plan/apply.rules" "$plan/rollback.rules"
        rmdir "$plan"
    fi
}
trap cleanup EXIT
trap 'exit 1' HUP INT TERM

iptables-save -t filter > "$plan/filter"
if ! awk '
    $1 == "-A" && $2 == "OUTPUT_IP" {
        if (NF != 6 || $3 != "-d" || $4 !~ /^[0-9.]+(\/[0-9]+)?$/ ||
            $5 != "-j" || $6 != "logdrop_ip") exit 1
        print
        rules++
    }
    END { if (rules < 2) exit 1 }
' "$plan/filter" > "$plan/original.rules"; then
    printf '%s\n' 'OUTPUT_IP must contain only IPv4 destination rules targeting logdrop_ip.' >&2
    exit 1
fi
awk '{ print $4 }' "$plan/original.rules" | sort -u > "$plan/destinations"
{
    printf 'create %s hash:net family inet\n' "$set_name"
    while IFS= read -r destination; do
        printf 'add %s %s\n' "$set_name" "$destination"
    done < "$plan/destinations"
} > "$plan/ipset.restore"
printf '*filter\n-F OUTPUT_IP\n-A OUTPUT_IP -m set --match-set %s dst -j logdrop_ip\nCOMMIT\n' \
    "$set_name" > "$plan/apply.rules"
{
    printf '*filter\n-F OUTPUT_IP\n'
    cat "$plan/original.rules"
    printf 'COMMIT\n'
} > "$plan/rollback.rules"

# Verify the generated set and both transactions without committing a rule.
ipset create "$set_name" hash:net family inet
created=1
while IFS= read -r destination; do
    ipset add "$set_name" "$destination"
    ipset test "$set_name" "$destination" >/dev/null 2>&1
done < "$plan/destinations"
iptables-restore --test --noflush < "$plan/apply.rules"
iptables-restore --test --noflush < "$plan/rollback.rules"
ipset destroy "$set_name"
created=0
rm "$plan/filter" "$plan/destinations"
ready=1
printf '%s\n' "$plan"
