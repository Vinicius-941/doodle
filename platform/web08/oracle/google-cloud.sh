#!/bin/sh
# Run in Google Cloud Shell only after reviewing billing and free allowances.
set -eu
: "${DOODLE_PROJECT:?Informe o ID do projeto Google Cloud}"
test "${1:-}" = provision || { echo 'Use provision para criar os recursos'; exit 2; }
export CLOUDSDK_CORE_PROJECT="$DOODLE_PROJECT"
gcloud services enable compute.googleapis.com iap.googleapis.com
gcloud compute networks create doodle-net --subnet-mode=custom
gcloud compute networks subnets create doodle-subnet --network=doodle-net --region=us-east1 --range=10.69.0.0/24 --stack-type=IPV4_IPV6 --ipv6-access-type=EXTERNAL --enable-private-ip-google-access
gcloud compute firewall-rules create doodle-iap --network=doodle-net --allow=tcp:22 --source-ranges=35.235.240.0/20 --target-tags=doodle-iap
gcloud compute instances create doodle --zone=us-east1-b --machine-type=e2-micro --subnet=doodle-subnet --stack-type=IPV4_IPV6 --no-address --tags=doodle-iap --no-service-account --no-scopes --image-family=debian-12 --image-project=debian-cloud --boot-disk-type=pd-standard --boot-disk-size=30GB --metadata=enable-oslogin=TRUE
echo 'gcloud compute ssh doodle --zone=us-east1-b --tunnel-through-iap'
