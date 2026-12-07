# Oracle Cloud (OCI) account and access, for `cloud/oci_launch.sh`

Every step here is yours: the sign-up, the card check, the CAPTCHA, the password, the API key upload, and every
`oci_launch.sh` command that starts or keeps a paid machine. The scripts never read, ask for, or store credentials.

Sources, read 2026-12-07: Oracle's docs pages *Sign Up for the Free Oracle Cloud Promotion*, *What Happens When the
Promotion Expires*, *Oracle Cloud Infrastructure Free Tier*, *Required Keys and OCIDs* (apisigningkey.htm), *Creating a
Limit Increase Request*, *Service Limits*; and the installed OCI CLI 3.97.1's own `oci setup config` source
(`oci_cli/cli_setup.py`). Points marked **unverified** were not established by those.

## 1. Sign up (browser, ~15 min)

1. Go to https://signup.oraclecloud.com.
2. Country, name, email. Oracle allows one cloud account per email address.
3. Do the "I am human" check, then **Verify my email**. The link in the email ("Confirm your Oracle cloud account") is
   valid for 30 minutes.
4. Password: 8-40 characters, with a lowercase letter, an uppercase letter, a digit and a special character. No spaces,
   no `` ` ~ < > \ ``, and not your name or email.
5. Cloud account name: any name. It becomes the tenancy name you type at each Console sign-in.
6. **Home region: this can't be changed later.** Pick one near you that offers `VM.Standard.E5.Flex` (for example
   US East (Ashburn) or US West (Phoenix)). **Unverified:** E5 availability in a given region. The Free Tier page says
   some free-trial resources, compute instances among them, are home-region-only.
7. Address and phone, then **Add payment verification method -> Credit Card**. You may see a small temporary hold.
   Oracle says the card is not charged unless you upgrade the account.
8. Accept the terms and choose **Start my free trial**. A welcome email follows, and the Console opens at
   https://cloud.oracle.com.

The free trial is **US$300 of credit, valid for 30 days**. When it expires (after 30 days, or when the credit is used
up), there is a 30-day grace period. During it, existing paid resources keep running, but you can't create new ones
unless you upgrade. Paid resources are reclaimed if you don't upgrade. To upgrade (Pay As You Go, no commitment), use
the **Upgrade** link in the Console's top banner, or click the Oracle Cloud logo and look for it in the right
sidebar.

Recommended: turn on multi-factor sign-in for the Console. **Unverified:** whether Oracle requires it for new accounts.

## 2. Check the service limits before the first launch

The launcher asks for 8 E5 OCPUs (16 vCPUs) and 256 GB of memory. The Service Limits page says Trial and Pay As You Go
tenancies get some limits as **Dynamic**: they start lower and grow with use. **Unverified:** whether a new trial
account allows this shape.

- To see your limits: the Console's **Limits, Quotas and Usage** page (Oracle's docs name the page; the menu path to it, under Governance, is **unverified**). Filter by service
  Compute and look for the E5 OCPU and memory rows in your availability domain.
- To ask for more: **Help menu (?) -> Request a limit increase**. If a launch hits a limit, the Console also prompts
  you to file a request. If the trial can't get the limit, upgrade to Pay As You Go first.
- Cost at this shape: about US$0.75 per hour on demand (**unverified**, third-party trackers). One timing loop takes
  20-30 h, so roughly US$15-25 per set; la-threads adds about 1.5 h. Boot volumes are billed while they exist, even
  when stopped.

## 3. Command-line access (Mac terminal, ~5 min)

The OCI CLI is already installed (`oci --version` gives 3.97.1).

1. In the Console, copy two IDs:
   - **Tenancy OCID**: Profile menu (top right) -> **Tenancy: <name>** -> Tenancy information -> Copy.
   - **User OCID**: Profile menu -> **User settings** -> User information -> Copy.
2. Run:

   ```bash
   oci setup config
   ```

   It asks, in order:
   - the config location (accept `~/.oci/config`)
   - the user OCID
   - the tenancy OCID
   - the region (your home region)
   - "Do you want to generate a new API Signing RSA key pair?" -- **Y**
   - the key directory (accept `~/.oci`) and the key name (accept the default)
   - a passphrase

   About the passphrase: if you set one and don't write it into the config, every `oci` call asks for it, and the
   launcher makes many calls. Choose either no passphrase (the key file is readable only by your account) or a
   passphrase saved in the config when it offers to save it. That is your call.
3. Upload the public key: Console -> Profile menu -> **User settings -> Tokens and keys -> Add API Key -> Paste a
   public key**. Paste the contents of `~/.oci/oci_api_key_public.pem`, then **Add**. The Console shows the key's
   fingerprint, which should equal the `fingerprint=` line in `~/.oci/config`.
4. Test with a read-only call (it prints your Object Storage namespace):

   ```bash
   oci os ns get
   ```

5. SSH key: the launcher uses `~/.ssh/id_ed25519.pub`, or `~/.ssh/id_rsa.pub` if that one is absent. This Mac already
   has `id_rsa.pub` (RSA 2048), so nothing to do. Set `SSH_PUBKEY=` to use another key.

## 4. Then the runs (each one bills; see `cloud/oci_launch.sh`'s header)

```bash
cloud/oci_launch.sh network
```

```bash
cloud/oci_launch.sh launch
```

```bash
cloud/oci_launch.sh push
```

```bash
cloud/oci_launch.sh setup
```

```bash
cloud/oci_launch.sh la-threads
```

```bash
cloud/oci_launch.sh run visible
```

`status`, `pull visible DEST`, `stop`, `start` and `terminate` are listed in the script's header. The loop stops the
machine when it ends; `terminate` deletes the machine and its disk.

## 5. Size the machine by stage

Each core (OCPU) and each GB of memory is billed by the hour, so size the machine to the stage that is running and
resize between stages (`cloud/oci_launch.sh resize OCPUS MEM_GB`). A resize reboots the machine (the CLI's
`instance update` help), so do it only between stages, never under a running loop. That loop holds its long-lived
OpenROAD session in memory from start to end. Measured on the first run, 2026-12-07 (`~/logs/runs.tsv` on the
instance, and the loop poller's memory samples):

| stage | cores it keeps busy | peak memory (largest process; whole stage) | time | fitting size |
|---|---|---|---|---|
| push, network, patch | ~1 | small | minutes | the smallest that launches |
| setup: inputs, pd39route, fork, deps | 1-2 | 1 GB; 53 GB counted with the page cache, which is reclaimable | ~10 min | as for the builds |
| setup: the two OpenROAD builds | ~14 (3400 CPU s in 240 s each) | 1.7 GB; 13-14 GB whole stage | ~4 min each at 16 vCPUs (setup ran at 8 OCPUs) | 8 OCPUs (16 vCPUs) / 32 GB |
| la-threads (idea #10) | up to 16 threads | 29 GB | 1.5 h | 8-16 OCPUs / 48 GB |
| timing loop, mempool_cluster | router 8 threads for ~10 min per route; OpenROAD 1 core for hours (Part 241) | 66 GB at the first slack session, still rising (the Mac's runs suggest 150-200+ GB, unverified on Linux) | 20-30 h | 8 OCPUs / the measured peak + ~20% |

So: launch small, at 8 OCPUs and 32 GB, for setup. Grow memory only right before the loop. Size the loop from the
peak the previous loop measured. The router's 8 threads set the loop's cores. OpenROAD's other hours use one core,
which suits burstable cores: billed at a 12.5% or 50% baseline, with bursts up to the full count, at most 1 h
continuous, not guaranteed (Oracle's *Burstable Instances* page). Whether the launcher's resize can switch a machine
to burstable is **unverified**.
